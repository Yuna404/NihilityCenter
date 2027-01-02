import QtQuick
import QtQuick.Controls.Basic

// A button that opens a list of choices.
AbstractButton {
    id: root

    property var values: []
    property var current
    property var label: value => String(value)
    signal picked(var value)

    implicitWidth: 230
    implicitHeight: 38
    text: label(current)
    opacity: enabled ? 1 : 0.45
    Accessible.role: Accessible.ComboBox
    onClicked: menu.opened ? menu.close() : menu.open()
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    background: Rectangle {
        radius: 12
        color: root.hovered || menu.opened ? theme.colors.surfaceHover : theme.colors.surfaceAlt
        border.width: root.visualFocus ? 2 : 0
        border.color: theme.colors.accent
        Behavior on color { ColorAnimation { duration: Motion.quick } }
        Ripple { control: root; radius: parent.radius }
    }
    contentItem: Item {
        Text { anchors { left: parent.left; leftMargin: 14; right: arrow.left; rightMargin: 8; verticalCenter: parent.verticalCenter } text: root.text; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; elide: Text.ElideRight }
        Icon { id: arrow; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } width: 14; height: 14; name: "back"; color: theme.quiet; rotation: menu.opened ? 90 : 270; Behavior on rotation { NumberAnimation { duration: Motion.quick } } }
    }

    Panel {
        id: menu
        // Under the button, or above it when the window ends there.
        readonly property bool above: { opened; return root.mapToItem(null, 0, 0).y + root.height + height + 12 > (root.Window.height ?? 0); }
        y: above ? -height - 6 : root.height + 6
        width: root.width
        transformOrigin: above ? Popup.Bottom : Popup.Top
        // The arrows moved it the last time.
        onAboutToShow: {
            list.currentIndex = root.values.indexOf(root.current);
            list.positionViewAtIndex(Math.max(0, list.currentIndex), ListView.Center);
        }

        contentItem: ListView {
            id: list
            focus: true // from the first image: a key can come before the end of the animation
            implicitHeight: Math.min(contentHeight, 252)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.values
            ScrollBar.vertical: ScrollBar { }
            Keys.onReturnPressed: if (currentItem) currentItem.clicked()
            Keys.onSpacePressed: if (currentItem) currentItem.clicked()

            delegate: AbstractButton {
                id: option
                required property var modelData
                required property int index
                readonly property bool active: modelData === root.current
                width: list.width
                height: 36
                text: root.label(modelData)
                Accessible.role: Accessible.ListItem
                onClicked: {
                    menu.close();
                    if (!active)
                        root.picked(modelData);
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: 9
                    color: option.active ? theme.colors.accentSoft : option.hovered ? theme.colors.surfaceHover : "transparent"
                    border.width: list.activeFocus && list.currentIndex === option.index ? 1 : 0
                    border.color: theme.colors.accent
                    Behavior on color { ColorAnimation { duration: Motion.quick } }
                }
                contentItem: Text { leftPadding: 8; rightPadding: 8; text: option.text; color: option.active ? theme.colors.accent : theme.colors.text; font.pixelSize: 14; font.weight: option.active ? Font.DemiBold : Font.Medium; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
            }
        }
    }
}
