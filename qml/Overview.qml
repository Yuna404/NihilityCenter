import QtQuick
import QtQuick.Controls.Basic

// The system at a glance.
Flickable {
    id: root

    readonly property var info: computer.read()
    readonly property var parts: report.parts()
    readonly property int columns: Math.max(1, Math.min(3, Math.floor(width / 205)))
    readonly property var facts: [
        ["version", info.version],
        ["generation", info.generation ? info.generation + "  ·  " + info.date.toLocaleString(Qt.locale(), Tr.french ? "d MMM yyyy, HH:mm" : "MMM d yyyy, HH:mm") : ""],
        ["kernel", info.kernel],
        ["computer", info.host],
        ["processor", parts.processor],
        ["card", parts.card],
        ["memory", parts.memory > 0 ? parts.memory + (Tr.french ? " Go" : " GB") : ""],
        ["space", info.size > 0 ? size(info.free) + " / " + size(info.size) : ""],
        ["yourApps", String(store.managed.length + store.flakes.length + appimages.items.filter(item => !item.missing).length)]
    ].filter(fact => fact[1])
    function size(bytes) { return Math.round(bytes / 1e9) + (Tr.french ? " Go" : " GB"); }

    clip: true
    contentHeight: content.implicitHeight + 24
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { }

    Column {
        id: content
        width: root.width - 12
        spacing: 22

        Row {
            width: parent.width
            spacing: 20
            Image { width: 72; height: 72; source: "data/nihility-center.svg"; sourceSize: Qt.size(144, 144) }
            Text {
                width: parent.width - 92
                anchors.verticalCenter: parent.verticalCenter
                text: root.info.name
                color: theme.colors.text
                font.pixelSize: 27
                font.weight: Font.Bold
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
        }

        Rectangle {
            visible: root.info.restart
            width: parent.width
            height: 40
            radius: 12
            color: theme.colors.warningSoft
            Text { anchors { fill: parent; leftMargin: 16; rightMargin: 16 } text: Tr.t("restart"); color: theme.colors.warning; font.pixelSize: 13; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
        }

        Grid {
            id: grid
            width: parent.width
            columns: root.columns
            spacing: 12
            Repeater {
                model: root.facts
                Rectangle {
                    id: card
                    required property var modelData
                    width: (grid.width + grid.spacing) / grid.columns - grid.spacing
                    height: 82
                    radius: 14
                    color: theme.card
                    border.width: 1
                    border.color: theme.colors.border
                    Column {
                        anchors { left: parent.left; right: parent.right; leftMargin: 18; rightMargin: 18; verticalCenter: parent.verticalCenter }
                        spacing: 5
                        Text { width: parent.width; text: Tr.t(card.modelData[0]); color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight }
                        Text { width: parent.width; text: card.modelData[1]; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 11; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                    }
                }
            }
        }
        // What people ask for before they help.
        CopyReport { text: Tr.t(copied ? "partsCopied" : "partsCopy"); tip: false }
    }
}
