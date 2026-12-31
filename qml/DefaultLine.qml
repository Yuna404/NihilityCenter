import QtQuick
import QtQuick.Controls.Basic

// One type of file: its extensions, its name, and the application that opens it.
Item {
    id: line
    property var type: ({ type: "", name: "", endings: [], app: {}, chosen: false })
    readonly property string title: Tr.words["dfType-" + type.type] ? Tr.t("dfType-" + type.type) : type.name.charAt(0).toUpperCase() + type.name.slice(1)
    readonly property bool named: type.endings.length === 0
    width: parent?.width ?? 0
    height: 56

    Column {
        anchors { left: parent.left; right: picker.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
        spacing: 3
        Text { width: parent.width; text: line.named ? line.title : line.type.endings.map(ending => "." + ending).join("  "); color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; elide: Text.ElideRight; textFormat: Text.PlainText }
        Text { visible: !line.named; width: parent.width; text: line.title; color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight; textFormat: Text.PlainText }
    }
    AppPicker {
        id: picker
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: Math.min(220, line.width * 0.48)
        leftPadding: 8
        rightPadding: 12
        text: line.type.app.name ?? Tr.t("dfNone")
        Accessible.name: (line.named ? line.title : line.type.endings.join(", ")) + ", " + text
        source: () => defaults.choicesFor(line.type.type).map(app => Object.assign(app, { group: Tr.t(app.fits ? "dfFits" : "dfRest") }))
        onPicked: app => defaults.choose(line.type.type, app.id)
        ToolTip.visible: hovered && !line.type.chosen && !!line.type.app.id
        ToolTip.text: Tr.t("dfAuto")
        ToolTip.delay: 600
        contentItem: Item {
            MenuIcon { id: icon; visible: !!line.type.app.id; anchors.verticalCenter: parent.verticalCenter; width: visible ? 24 : 6; height: 24; source: line.type.app.icon ?? ""; name: picker.text }
            Text { anchors { left: icon.right; leftMargin: 9; right: arrow.left; rightMargin: 6; verticalCenter: parent.verticalCenter } text: picker.text; color: line.type.chosen ? theme.colors.text : theme.colors.textMuted; font.pixelSize: 13; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
            Icon { id: arrow; anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: 12; height: 12; name: "back"; color: theme.quiet; rotation: 270 }
        }
    }
}
