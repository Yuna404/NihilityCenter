import QtQuick
import QtQuick.Controls.Basic

// A page of settings of Niri or Umbriel: its title, the way back, what went wrong, then its content.
Item {
    id: root

    property string title
    property string text
    property alias actions: buttons.data // on the right of the title
    default property alias content: content.data
    property alias view: page
    property bool ready: compositor.ready
    property bool compositing: true // false for a page that is not about the compositor

    Component.onCompleted: if (compositing) compositor.refresh()
    onTitleChanged: page.contentY = 0

    Flickable {
        id: page
        anchors.fill: parent
        clip: true
        contentHeight: all.implicitHeight + 24
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { }

        Column {
            id: all
            width: page.width - 12
            spacing: 18

            Column {
                width: parent.width
                spacing: 6
                Item {
                    id: top
                    // Without room for both, the buttons go under the title.
                    readonly property bool narrow: buttons.width > 0 && width < title.implicitWidth + buttons.width + 16
                    width: parent.width
                    height: narrow ? title.height + buttons.height + 10 : Math.max(title.height, buttons.height)
                    Text { id: title; width: top.narrow ? parent.width : parent.width - buttons.width - 16; text: root.title; color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold; elide: Text.ElideRight }
                    Row {
                        id: buttons
                        x: top.narrow ? 0 : parent.width - width
                        y: top.narrow ? title.height + 10 : 0
                        layoutDirection: top.narrow ? Qt.LeftToRight : Qt.RightToLeft
                        spacing: 10
                        PushButton { visible: root.compositing && compositor.canUndo; kind: "soft"; text: Tr.t("cmpUndo"); onClicked: compositor.undo() }
                    }
                }
                Text { visible: text !== ""; width: parent.width; text: root.text; color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            }

            Rectangle {
                visible: root.compositing && compositor.problem !== ""
                width: parent.width
                height: trouble.implicitHeight + 24
                radius: 12
                color: theme.colors.warningSoft
                Text { id: trouble; anchors { left: parent.left; right: parent.right; margins: 16; verticalCenter: parent.verticalCenter } text: compositor.problem ? Tr.t("cmpProblem-" + compositor.problem).arg(compositor.name) : ""; color: theme.colors.warning; font.pixelSize: 13; wrapMode: Text.WordWrap }
            }

            Column {
                id: content
                visible: root.ready
                width: parent.width
                spacing: 18
            }
        }
    }
    Message { visible: !root.ready; icon: "settings"; title: Tr.t("cmpLoading") }
}
