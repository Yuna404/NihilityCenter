import QtQuick
import QtQuick.Controls.Basic

// One line of text. "accepted" and "editingFinished" say when it is done.
TextField {
    id: root
    ContextMenu.menu: null
    ContextMenu.onRequested: place => EditMenu.show(root, place)
    property bool finder: false // the search of its page: Ctrl+F goes there, Escape empties it
    implicitWidth: 230
    implicitHeight: 38
    leftPadding: 14
    rightPadding: 14
    color: theme.colors.text
    placeholderTextColor: theme.colors.textMuted
    selectionColor: theme.colors.accent
    selectedTextColor: theme.colors.onAccent
    font.pixelSize: 14
    opacity: enabled ? 1 : 0.45
    Shortcut { enabled: root.finder && root.visible; sequences: [StandardKey.Find]; onActivated: root.forceActiveFocus(Qt.ShortcutFocusReason) }
    Keys.onEscapePressed: event => { event.accepted = finder && text !== ""; if (event.accepted) clear(); }
    background: Rectangle {
        radius: 12
        color: theme.colors.surfaceAlt
        border.width: root.activeFocus ? 2 : 0
        border.color: theme.colors.accent
    }
}
