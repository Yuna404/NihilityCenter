import QtQuick

// Puts the last change back, also with Ctrl+Z. "of" remembers the changes: "compositor" or "defaults".
PushButton {
    id: root
    required property var of
    property bool active: true
    visible: active && of.canUndo
    kind: "soft"
    text: Tr.t("cmpUndo")
    onClicked: of.undo()
    Shortcut { sequences: [StandardKey.Undo]; enabled: root.visible; onActivated: root.of.undo() }
}
