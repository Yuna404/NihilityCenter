import QtQuick
import QtQuick.Controls.Basic

// Variables to paste in a launcher. Steam wants one line, the others a list of names and values.
Column {
    id: root
    property var variables: [] // [name, value]
    property string launcher: "steam"
    property bool copied: false
    readonly property string line: variables.map(one => one[0] + "=" + (/^[\w.:,+-]*$/.test(one[1]) ? one[1] : "'" + one[1].replace(/'/g, "'\\''") + "'")).join(" ") + " %command%"
    width: parent?.width ?? 0
    spacing: 12
    onLineChanged: copied = false
    onLauncherChanged: copied = false
    function copy(text) { gaming.copy(text); copied = true; calm.restart(); }
    Timer { id: calm; interval: 2500; onTriggered: root.copied = false }

    component Cell: Rectangle {
        id: cell
        property string text
        property bool all: false
        width: parent.width
        height: words.implicitHeight + 24
        radius: 12
        color: theme.colors.window
        border.width: 1
        border.color: theme.colors.border
        TextEdit { id: words; ContextMenu.onRequested: place => EditMenu.show(words, place); anchors { left: parent.left; right: button.left; leftMargin: 16; rightMargin: 12; verticalCenter: parent.verticalCenter } text: cell.text; readOnly: true; selectByMouse: true; color: theme.colors.text; selectionColor: theme.colors.accent; selectedTextColor: theme.colors.onAccent; font.family: "monospace"; font.pixelSize: 13; wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere; textFormat: TextEdit.PlainText }
        PushButton { id: button; anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } implicitHeight: 32; leftPadding: 14; rightPadding: 14; font.pixelSize: 13; kind: cell.all ? "primary" : "soft"; text: Tr.t(root.copied && cell.all ? "gmCopied" : "gmCopy"); Accessible.name: text + " " + cell.text; onClicked: root.copy(cell.text) }
    }

    Segments { name: Tr.t("gmLauncher"); values: ["steam", "heroic", "lutris"]; current: root.launcher; label: value => ({ steam: "Steam", heroic: "Heroic", lutris: "Lutris" })[value]; onPicked: value => root.launcher = value }
    Cell { visible: root.launcher === "steam"; all: true; text: root.line }
    Repeater {
        model: root.launcher === "steam" ? [] : root.variables
        Row {
            id: pair
            required property var modelData
            width: root.width
            spacing: 10
            Item { width: (parent.width - 10) * 0.66; height: key.height; Cell { id: key; text: pair.modelData[0] } }
            Item { width: (parent.width - 10) * 0.34; height: val.height; Cell { id: val; text: pair.modelData[1] } }
        }
    }
    Text { width: parent.width; text: Tr.t("gmPaste-" + root.launcher); color: theme.quiet; font.pixelSize: 13; lineHeight: 1.1; wrapMode: Text.WordWrap }
}
