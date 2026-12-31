import QtQuick
import QtQuick.Controls.Basic

// A button that opens the applications, with a search. The windows that are open come first.
PushButton {
    id: root
    property bool windows: false
    property var without: app => false // the ones that are not proposed
    property var source: null // a function that gives other applications: "name", "icon", "group"
    signal picked(var app) // "name", "icon", "command" and "names", what its windows are called

    readonly property var items: {
        if (source)
            return menu.opened ? source().filter(app => app.name.toLowerCase().includes(search.text.trim().toLowerCase())) : [];
        const open = !windows ? [] : [...new Set(compositor.windows.map(window => window.app))].map(id => {
            const app = compositor.who(compositor.expression([id]));
            return { name: app.name, icon: app.icon, command: "", names: [id], group: Tr.t("pickOpen") };
        });
        const others = compositor.apps.filter(app => !open.some(one => one.names[0] === app.id || one.names[0] === app.class))
            .map(app => ({ name: app.name, icon: app.icon, command: app.command, names: [app.id, app.class], group: Tr.t("pickAll") }));
        const text = search.text.trim();
        const found = open.concat(others).filter(app => !without(app) && (app.name + " " + app.names.join(" ")).toLowerCase().includes(text.toLowerCase()));
        // Not in the menu: its name can still be written.
        return windows && text !== "" && !found.some(app => app.names.includes(text)) ? found.concat([{ name: text, icon: "", command: "", names: [text], group: Tr.t("pickOther") }]) : found;
    }
    kind: "soft"
    onClicked: menu.opened ? menu.close() : menu.open()

    Panel {
        id: menu
        readonly property bool above: { opened; return root.mapToItem(null, 0, 0).y + root.height + height + 12 > (root.Window.height ?? 0); }
        y: above ? -height - 6 : root.height + 6
        width: 320
        transformOrigin: above ? Popup.BottomLeft : Popup.TopLeft
        focus: true
        onAboutToShow: { search.clear(); if (root.windows) compositor.refreshWindows(); }
        onOpened: search.forceActiveFocus()
        contentItem: Column {
            spacing: 6
            Field { id: search; width: parent.width; placeholderText: Tr.t("pickSearch"); onAccepted: if (list.count > 0) list.take(root.items[Math.max(0, list.currentIndex)]); Keys.onDownPressed: list.incrementCurrentIndex(); Keys.onUpPressed: list.decrementCurrentIndex() }
            ListView {
                id: list
                function take(app) { menu.close(); root.picked(app); }
                width: parent.width
                height: 268
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.items
                currentIndex: 0
                ScrollBar.vertical: ScrollBar { }
                delegate: AbstractButton {
                    id: option
                    required property var modelData
                    required property int index
                    width: list.width
                    readonly property int head: index === 0 || root.items[index - 1]?.group !== modelData.group ? 28 : 0
                    height: 42 + head
                    topPadding: head
                    text: modelData.name
                    Accessible.role: Accessible.ListItem
                    onClicked: list.take(modelData)
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    background: Item { Rectangle { y: option.head; width: parent.width; height: 42; radius: 9; color: option.hovered || option.ListView.isCurrentItem ? theme.colors.surfaceHover : "transparent" } Text { visible: option.head > 0; x: 8; height: 28; verticalAlignment: Text.AlignVCenter; text: option.modelData.group; color: theme.quiet; font.pixelSize: 12; font.weight: Font.DemiBold } }
                    contentItem: Item {
                        MenuIcon { id: icon; x: 8; anchors.verticalCenter: parent.verticalCenter; width: 26; height: 26; source: option.modelData.icon; name: option.text }
                        Text { anchors { left: icon.right; leftMargin: 10; right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: option.text; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                    }
                }
                Text { visible: list.count === 0; anchors.centerIn: parent; text: Tr.t("pickNothing"); color: theme.quiet; font.pixelSize: 13 }
            }
        }
    }
}
