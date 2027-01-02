import QtQuick
import QtQuick.Controls.Basic

Item {
    id: root

    signal opened(string key)
    property int current: 0
    readonly property var categories: [
        ["games", "Game"], ["browsers", "WebBrowser"], ["chat", "InstantMessaging"], ["music", "Audio"],
        ["video", "Video"], ["creation", "Graphics"], ["office", "Office"], ["development", "Development"],
        ["education", "Education"], ["tools", "Utility"], ["system", "System"]
    ]

    Flow {
        id: chips
        width: parent.width
        spacing: 8
        Repeater {
            model: root.categories
            AbstractButton {
                id: chip
                required property var modelData
                required property int index
                readonly property bool active: root.current === index
                Accessible.name: label.text
                implicitWidth: label.implicitWidth + 28
                implicitHeight: 34
                onClicked: {
                    if (!active) {
                        root.current = index;
                        change.restart();
                    }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: height / 2
                    color: chip.active ? theme.colors.accent : chip.hovered ? theme.cardHover : theme.card
                    border.width: chip.active ? 0 : 1
                    border.color: chip.visualFocus ? theme.colors.accent : theme.colors.border
                    Behavior on color { ColorAnimation { duration: Motion.quick } }
                    Ripple { control: chip; radius: parent.radius; tone: label.color }
                }
                contentItem: Text {
                    id: label
                    text: Tr.t(chip.modelData[0])
                    color: chip.active ? theme.colors.onAccent : theme.colors.text
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }

    Item {
        anchors { top: chips.bottom; topMargin: 18; left: parent.left; right: parent.right; bottom: parent.bottom }
        AppGrid {
            id: grid
            width: parent.width
            height: parent.height
            apps: catalog.count > 0 ? catalog.category(root.categories[root.current][1]) : []
            onOpened: key => root.opened(key)
            Entrance { id: change; page: grid; dy: 10 }
        }
        Message { visible: catalog.nixReady && catalog.count > 0 && grid.apps.length === 0; icon: "grid"; title: Tr.t("browseEmpty"); text: Tr.t("browseEmptyText") }
    }
}
