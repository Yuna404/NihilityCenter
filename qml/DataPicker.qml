import QtQuick
import QtQuick.Controls.Basic

// What an application wrote in the home folder, to delete with it. Nothing is ticked beforehand.
Column {
    id: root

    property real room: 300 // for the list
    property bool later: false // the application only leaves at the next rebuild
    property bool several: false
    property var ticked: ({})
    readonly property bool found: !leftovers.searching && leftovers.items.length > 0
    readonly property alias wanted: withData.checked
    readonly property var picked: wanted ? leftovers.items.filter(item => ticked[item.path] ?? item.sure) : []
    readonly property var chosen: picked.map(item => item.path)
    readonly property real size: picked.reduce((sum, item) => sum + item.size, 0)

    spacing: 14

    function look(key, packageName) { lookAll([{ key: key, packageName: packageName }]); }
    function lookAll(entries) {
        ticked = ({});
        withData.checked = false;
        leftovers.searchAll(entries);
    }

    Text {
        visible: leftovers.searching || leftovers.items.length === 0
        width: parent.width
        text: Tr.t(leftovers.searching ? "dataSearching" : "dataNone")
        color: theme.quiet
        font.pixelSize: 14
        wrapMode: Text.WordWrap
    }
    Check {
        id: withData
        visible: root.found
        width: parent.width
        text: Tr.t(root.several ? "dataAlsoAll" : "dataAlso") + (root.chosen.length > 0 ? "  ·  " + Tr.size(root.size) : "")
    }
    Flickable {
        visible: withData.visible
        width: parent.width
        height: Math.min(contentHeight, root.room)
        contentHeight: rows.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { }
        Column {
            id: rows
            width: parent.width - 12
            spacing: 8
            Repeater {
                model: leftovers.items
                Rectangle {
                    id: row
                    required property var modelData
                    width: rows.width
                    height: about.implicitHeight + 24
                    radius: 14
                    color: theme.colors.surface
                    border.width: 1
                    border.color: theme.colors.border
                    Column {
                        id: about
                        anchors { left: parent.left; right: parent.right; margins: 14; verticalCenter: parent.verticalCenter }
                        spacing: 4
                        Check {
                            width: parent.width
                            enabled: withData.checked
                            opacity: enabled ? 1 : 0.6
                            font.pixelSize: 13
                            checked: withData.checked && (root.ticked[row.modelData.path] ?? row.modelData.sure)
                            text: row.modelData.shown + "  ·  " + Tr.size(row.modelData.size)
                            onToggled: root.ticked = Object.assign({}, root.ticked, { [row.modelData.path]: checked })
                        }
                        Text { visible: !row.modelData.sure; width: parent.width; leftPadding: 36; text: Tr.t("dataUnsure"); color: theme.colors.warning; font.pixelSize: 12; wrapMode: Text.WordWrap }
                    }
                }
            }
        }
    }
    Text { visible: withData.visible && withData.checked; width: parent.width; text: Tr.t(root.several ? "dataForeverAll" : "dataForever") + (root.later ? " " + Tr.t(root.several ? "dataLaterAll" : "dataLater") : ""); color: theme.colors.warning; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
}
