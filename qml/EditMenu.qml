pragma Singleton
import QtQuick
import QtQuick.Controls.Basic

// The menu of the right click in a text, one for all of them: the one of Qt is white and in English.
Menu {
    id: menu
    property Item editor
    readonly property bool hidden: (editor?.echoMode ?? TextInput.Normal) !== TextInput.Normal // a password is not copied
    readonly property bool selected: (editor?.selectedText ?? "") !== ""

    function show(item, place) {
        editor = item;
        item.forceActiveFocus(Qt.PopupFocusReason);
        popup(item, place);
    }

    component Line: MenuItem {
        id: line
        property bool shown: true
        visible: shown
        height: shown ? 34 : 0
        leftPadding: 12
        rightPadding: 12
        opacity: enabled ? 1 : 0.45
        contentItem: Text { text: line.text; color: theme.colors.text; font.pixelSize: 13; verticalAlignment: Text.AlignVCenter }
        background: Rectangle { radius: 8; color: line.highlighted ? theme.colors.surfaceAlt : "transparent" }
    }

    popupType: Popup.Item
    padding: 4
    width: 190
    background: Glass { radius: 12 }
    Line { shown: !menu.editor?.readOnly; text: Tr.t("cut"); enabled: menu.selected && !menu.hidden; onTriggered: menu.editor.cut() }
    Line { text: Tr.t("copy"); enabled: menu.selected && !menu.hidden; onTriggered: menu.editor.copy() }
    Line { shown: !menu.editor?.readOnly; text: Tr.t("paste"); enabled: menu.editor?.canPaste ?? false; onTriggered: menu.editor.paste() }
    Line { text: Tr.t("selectAll"); enabled: (menu.editor?.length ?? 0) > 0; onTriggered: menu.editor.selectAll() }
}
