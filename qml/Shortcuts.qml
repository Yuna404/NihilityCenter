import QtQuick
import QtQuick.Controls.Basic

// The shortcuts of the keyboard, in words when their action is known.
TunePage {
    id: root
    property string query: ""
    title: Tr.t("shortcuts")
    text: Tr.t("shortcutsText")
    actions: PushButton { text: Tr.t("keyAdd"); onClicked: sheet.show(null) }

    function told(shortcut) {
        const app = shortcut.command ? compositor.apps.find(app => app.command === shortcut.action) : null;
        if (shortcut.command)
            return app ? Tr.t("keyOpens").arg(app.name) : Tr.t("keyRuns").arg(shortcut.action);
        const known = compositor.actions.find(action => action.action === shortcut.action);
        return known ? Tr.action(known) : shortcut.action;
    }

    Field { width: Math.min(420, parent.width); placeholderText: Tr.t("keySearch"); onTextChanged: root.query = text.trim().toLowerCase() }

    Rectangle {
        readonly property var items: compositor.shortcuts.filter(one => root.query === "" || (one.keys + " " + root.told(one) + " " + one.action).toLowerCase().includes(root.query))
        id: card
        visible: items.length > 0
        width: parent.width
        height: list.implicitHeight + 16
        radius: 16
        color: theme.colors.surface
        border.width: 1
        border.color: theme.colors.border
        Column {
            id: list
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
            Repeater {
                model: card.items
                AbstractButton {
                    id: row
                    required property var modelData
                    width: parent.width
                    height: 46
                    text: root.told(modelData)
                    Accessible.name: modelData.keys + ", " + text
                    onClicked: sheet.show(modelData)
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    background: Rectangle {
                        radius: 11
                        color: row.hovered ? theme.colors.surfaceHover : "transparent"
                        border.width: row.visualFocus ? 2 : 0
                        border.color: theme.colors.accent
                        Ripple { control: row; radius: parent.radius }
                    }
                    contentItem: Item {
                        Row {
                            id: keys
                            anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                            spacing: 5
                            Repeater {
                                model: row.modelData.keys.split("+")
                                Rectangle {
                                    required property string modelData
                                    width: Math.max(28, key.implicitWidth + 16)
                                    height: 26
                                    radius: 7
                                    color: theme.colors.surfaceAlt
                                    Text { id: key; anchors.centerIn: parent; text: parent.modelData; color: theme.colors.text; font.pixelSize: 12; font.weight: Font.Medium; textFormat: Text.PlainText }
                                }
                            }
                        }
                        Text { anchors { left: parent.left; leftMargin: Math.max(270, keys.width + 28); right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: row.text; color: theme.quiet; font.pixelSize: 14; elide: Text.ElideRight; textFormat: Text.PlainText }
                    }
                }
            }
        }
    }

    ShortcutSheet { id: sheet; told: root.told }
}
