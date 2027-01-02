import QtQuick
import QtQuick.Controls.Basic

// The themes of the pointer, with what they look like.
Column {
    id: root
    property var themes: []
    property string current
    property bool all: false
    signal picked(string theme)
    readonly property var list: { const others = themes.filter(theme => theme !== current); return current ? [current].concat(others) : others; }

    width: parent?.width ?? 0
    topPadding: 6
    bottomPadding: 10
    spacing: 12
    Grid {
        id: grid
        width: parent.width
        columns: Math.max(1, Math.floor((width + 10) / 250))
        spacing: 10
        Repeater {
            model: root.all ? root.list : root.list.slice(0, grid.columns * 3)
            AbstractButton {
                id: tile
                required property string modelData
                readonly property bool active: modelData === root.current
                width: (grid.width - (grid.columns - 1) * 10) / grid.columns
                height: 96
                text: modelData
                Accessible.role: Accessible.RadioButton
                Accessible.checked: active
                onClicked: if (!active) root.picked(modelData)
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: 13
                    color: tile.active ? theme.colors.accentSoft : tile.hovered ? theme.colors.surfaceHover : theme.colors.surfaceAlt
                    border.width: tile.active || tile.visualFocus ? 2 : 0
                    border.color: tile.active ? theme.colors.accent : theme.colors.text
                    Behavior on color { ColorAnimation { duration: Motion.quick } }
                    Ripple { control: tile; radius: parent.radius }
                }
                contentItem: Item {
                    Row {
                        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 14 }
                        spacing: 16
                        Repeater {
                            model: ["arrow", "hand", "text", "wait"]
                            Image { visible: root.themes.includes(tile.modelData); required property string modelData; width: 34; height: 34; asynchronous: true; source: "image://pointer/" + encodeURIComponent(tile.modelData) + "/" + modelData; sourceSize: Qt.size(48, 48); fillMode: Image.PreserveAspectFit; mipmap: true }
                        }
                    }
                    Text { visible: !root.themes.includes(tile.modelData); anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 24 } text: Tr.t("pointerGone"); color: theme.quiet; font.pixelSize: 12 }
                    Text { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 12 } horizontalAlignment: Text.AlignHCenter; text: tile.text; color: tile.active ? theme.colors.accent : theme.colors.text; font.pixelSize: 13; font.weight: tile.active ? Font.DemiBold : Font.Medium; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                }
            }
        }
    }
    Setting {
        name: Tr.t("pointerAdd")
        note: Tr.t("pointerAddText")
        Row {
            spacing: 10
            PushButton { kind: "soft"; enabled: !windowsPointers.busy; text: Tr.t(windowsPointers.busy ? "pointerBusy" : "pointerZip"); onClicked: chooser.source = "FilePicker.qml" }
            PushButton { kind: "soft"; enabled: !windowsPointers.busy; text: Tr.t("pointerFolder"); onClicked: chooser.source = "FolderPicker.qml" }
        }
    }
    Note { visible: windowsPointers.added.length > 0; good: true; title: Tr.t("pointerAdded").arg(windowsPointers.added.join(", ")); text: Tr.t("pointerAddedText"); PushButton { kind: "soft"; text: Tr.t("prOk"); onClicked: windowsPointers.acknowledge() } }
    Note { visible: windowsPointers.problem !== ""; text: windowsPointers.problem ? Tr.t("pointerProblem-" + windowsPointers.problem) : ""; PushButton { kind: "soft"; text: Tr.t("prOk"); onClicked: windowsPointers.acknowledge() } }
    Loader {
        id: chooser
        function done(address) { source = ""; if (address) windowsPointers.add(address); }
        visible: false
        onLoaded: {
            item.title = Tr.t("pointerAdd");
            if (source.toString().endsWith("FilePicker.qml"))
                item.nameFilters = ["Zip (*.zip *.ZIP)", "* (*)"];
            item.open();
        }
        Connections { target: chooser.item; function onPicked(address) { chooser.done(address.toString()); } function onClosed() { chooser.done(""); } }
    }
    PushButton { visible: root.list.length > grid.columns * 3; kind: "soft"; text: root.all ? Tr.t("pointerLess") : Tr.t("pointerAll").arg(root.list.length); onClicked: root.all = !root.all }
}
