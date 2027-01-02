import QtQuick
import QtQuick.Controls.Basic

// A page of settings of Niri or Umbriel: its title, the way back, its content, and what went wrong.
Item {
    id: root

    property string title
    property string text
    property alias actions: buttons.data // on the right of the title
    default property alias content: content.data
    property alias view: page
    property bool ready: compositor.ready
    property bool compositing: true // false for a page that is not about the compositor
    // On a large screen, a setting stays near its name. A page of cards takes all the room.
    property bool cards: false
    readonly property real most: cards ? Infinity : 1200
    // What went wrong. At the bottom of the window: always in sight, and nothing moves under the pointer.
    property string problem: compositing && compositor.problem ? Tr.t("cmpProblem-" + compositor.problem).arg(compositor.name) : ""

    Component.onCompleted: if (compositing) compositor.refresh()
    onTitleChanged: page.contentY = 0

    Flickable {
        id: page
        anchors.fill: parent
        clip: true
        contentHeight: all.implicitHeight + 24 + (root.problem ? trouble.height : 0)
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { }

        Column {
            id: all
            width: Math.min(page.width - 12, root.most)
            x: (page.width - 12 - width) / 2
            spacing: 18

            Column {
                width: parent.width
                spacing: 6
                Item {
                    id: top
                    // Without room for both, the buttons go under the title.
                    readonly property bool narrow: buttons.width > 0 && width < title.implicitWidth + buttons.width + 16
                    width: parent.width
                    height: narrow ? title.height + buttons.height + 10 : Math.max(title.height, 38) // the same with and without buttons
                    Text { id: title; width: top.narrow ? parent.width : parent.width - buttons.width - 16; text: root.title; color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold; elide: Text.ElideRight }
                    Row {
                        id: buttons
                        x: top.narrow ? 0 : parent.width - width
                        y: top.narrow ? title.height + 10 : 0
                        // "Undo" comes and goes: the button of the page stays under the pointer.
                        layoutDirection: top.narrow ? Qt.RightToLeft : Qt.LeftToRight
                        spacing: 10
                        UndoButton { of: compositor; active: root.compositing }
                    }
                }
                Text { visible: text !== ""; width: parent.width; text: root.text; color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            }

            Column {
                id: content
                visible: root.ready
                width: parent.width
                spacing: 18
            }
        }
    }
    Rectangle {
        id: trouble
        anchors.bottom: parent.bottom
        x: all.x
        width: all.width
        height: words.height
        radius: words.radius
        visible: root.problem !== ""
        color: theme.colors.surface // the page does not show through
        Note { id: words; text: root.problem }
    }
    Message { visible: !root.ready; icon: "settings"; title: Tr.t("cmpLoading") }
}
