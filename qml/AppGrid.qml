import QtQuick
import QtQuick.Controls.Basic

GridView {
    id: root

    property var apps: []
    readonly property int columns: Math.max(1, Math.floor(width / 290))
    property Selection selection: null
    signal opened(string key)

    model: apps
    clip: true
    reuseItems: true
    cellWidth: width / columns
    cellHeight: 116
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { }

    delegate: Item {
        id: cell
        required property var modelData
        width: root.cellWidth
        height: root.cellHeight
        AppCard {
            anchors { fill: parent; rightMargin: 12; bottomMargin: 12 }
            app: cell.modelData
            onOpened: key => root.opened(key)
            SelectMark { selection: root.selection; key: cell.modelData.entry ?? "" }
        }
    }
}
