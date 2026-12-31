import QtQuick
import QtQuick.Controls.Basic

// A group of a page: a title, then its lines. With "foldable", the title opens and closes it.
Rectangle {
    id: card
    property string title
    property string symbol: ""
    property string aside: "" // on the right of the title
    property bool foldable: false
    property bool open: true
    default property alias content: inside.data
    width: parent?.width ?? 0
    height: all.implicitHeight + 28
    radius: 16
    color: theme.colors.surface
    border.width: 1
    border.color: theme.colors.border
    Column {
        id: all
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14; leftMargin: 20; rightMargin: 20 }
        AbstractButton {
            id: heading
            visible: card.title !== ""
            width: parent.width
            height: 32
            enabled: card.foldable
            text: card.title
            onClicked: card.open = !card.open
            HoverHandler { enabled: heading.enabled; cursorShape: Qt.PointingHandCursor }
            contentItem: Item {
                Icon { id: sign; visible: card.symbol !== ""; anchors.verticalCenter: parent.verticalCenter; width: visible ? 18 : 0; height: 18; name: card.symbol; color: theme.colors.accent }
                Text { anchors { left: sign.right; leftMargin: sign.visible ? 10 : 0; verticalCenter: parent.verticalCenter } text: heading.text; color: heading.visualFocus ? theme.colors.text : theme.colors.accent; font.pixelSize: 13; font.weight: Font.DemiBold }
                Text { anchors { right: arrow.left; rightMargin: 10; verticalCenter: parent.verticalCenter } text: card.aside; color: theme.quiet; font.pixelSize: 12 }
                Icon { id: arrow; visible: card.foldable; anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: 14; height: 14; name: "back"; color: theme.quiet; rotation: card.open ? 270 : 180 }
            }
        }
        Column { id: inside; visible: card.open; width: parent.width }
    }
}
