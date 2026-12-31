import QtQuick
import QtQuick.Controls.Basic

// The application that opens each kind of file.
TunePage {
    id: root
    title: Tr.t("defaults")
    text: Tr.t("dfText")
    compositing: false
    ready: true
    actions: PushButton { visible: defaults.canUndo; kind: "soft"; text: Tr.t("cmpUndo"); onClicked: defaults.undo() }

    readonly property var found: { defaults.kinds; return defaults.search(search.text); }

    Component.onCompleted: defaults.refresh()
    // An application can be installed, or chosen elsewhere, while the page is open.
    Connections { target: Qt.application; function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) defaults.refresh(); } }

    Note { visible: defaults.problem !== ""; text: defaults.problem ? Tr.t("dfProblem-" + defaults.problem) : "" }

    Field { id: search; width: Math.min(parent.width, 420); implicitHeight: 42; placeholderText: Tr.t("dfSearch"); Accessible.name: placeholderText; Keys.onEscapePressed: clear() }

    TuneCard {
        visible: search.text.trim() !== ""
        title: Tr.t("dfFound")
        Text { visible: root.found.length === 0; topPadding: 6; text: Tr.t("dfNothing"); color: theme.quiet; font.pixelSize: 13 }
        Repeater {
            model: root.found.length
            DefaultLine { required property int index; type: root.found[index] ?? ({ type: "", name: "", endings: [], app: {}, chosen: false }) }
        }
    }

    Grid {
        id: grid
        visible: search.text.trim() === ""
        width: parent.width
        columns: Math.max(1, Math.min(4, Math.floor(width / 230)))
        spacing: 14
        Repeater {
            model: defaults.kinds.length
            AbstractButton {
                id: card
                required property int index
                readonly property var kind: defaults.kinds[index] ?? ({ id: "", icon: "", app: {}, others: 0, chosen: false, types: [] })
                // A few extensions, one for each type.
                readonly property string sample: kind.types.map(type => type.endings[0]).filter(ending => ending).slice(0, 4).map(ending => "." + ending).join("  ")
                width: (grid.width + grid.spacing) / grid.columns - grid.spacing
                height: 138
                text: kind.id ? Tr.t("dfKind-" + kind.id) : ""
                Accessible.name: text + ", " + who.text
                onClicked: sheet.show(kind.id)
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                ToolTip.visible: hovered && !kind.chosen && !!kind.app.id
                ToolTip.text: Tr.t("dfAuto")
                ToolTip.delay: 600
                background: Rectangle {
                    radius: 18
                    color: card.hovered ? theme.colors.surfaceHover : theme.colors.surface
                    border.width: card.visualFocus ? 2 : 1
                    border.color: card.hovered || card.visualFocus ? theme.colors.accent : theme.colors.border
                    Behavior on color { ColorAnimation { duration: Motion.quick } }
                    Behavior on border.color { ColorAnimation { duration: Motion.quick } }
                    Ripple { control: card; radius: parent.radius }
                }
                contentItem: Item {
                    Rectangle {
                        id: badge
                        x: 16
                        y: 16
                        width: 42
                        height: 42
                        radius: 13
                        color: theme.colors.accentSoft
                        Icon { anchors.centerIn: parent; width: 22; height: 22; name: card.kind.icon; color: theme.colors.accent }
                    }
                    Column {
                        anchors { left: badge.right; leftMargin: 12; right: parent.right; rightMargin: 14; verticalCenter: badge.verticalCenter }
                        spacing: 3
                        Text { width: parent.width; text: card.text; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.Bold; elide: Text.ElideRight }
                        Text { visible: text !== ""; width: parent.width; text: card.sample; color: theme.colors.textMuted; font.pixelSize: 11; elide: Text.ElideRight }
                    }
                    Rectangle {
                        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 10 }
                        height: 48
                        radius: 13
                        color: theme.colors.surfaceAlt
                        MenuIcon { id: icon; visible: !!card.kind.app.id; x: 9; anchors.verticalCenter: parent.verticalCenter; width: visible ? 30 : 0; height: 30; source: card.kind.app.icon ?? ""; name: who.text }
                        Text { id: who; anchors { left: icon.right; leftMargin: icon.visible ? 10 : 6; right: more.left; rightMargin: 8; verticalCenter: parent.verticalCenter } text: card.kind.app.name ?? Tr.t("dfNone"); color: card.kind.app.id && card.kind.chosen ? theme.colors.text : theme.colors.textMuted; font.pixelSize: 13; font.weight: Font.DemiBold; elide: Text.ElideRight; textFormat: Text.PlainText }
                        Text { id: more; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: card.kind.others > 0 ? "+" + card.kind.others : ""; color: theme.colors.textMuted; font.pixelSize: 12 }
                    }
                }
            }
        }
    }

    DefaultSheet { id: sheet }
}
