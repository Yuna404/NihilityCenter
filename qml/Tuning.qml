import QtQuick
import QtQuick.Controls.Basic

// The settings of one page, in groups. The compositor uses each one as soon as it is changed.
TunePage {
    id: root

    required property string page
    readonly property var items: compositor.pages[page] ?? []
    readonly property var groups: [...new Set(items.map(item => item.group))]
    readonly property bool long: page === "more"
    property string query: ""

    function fits(item) { return query === "" || item.path.toLowerCase().includes(query.toLowerCase()); }

    title: Tr.t(page)
    text: page ? Tr.t(page + "Text").arg(compositor.name) : ""
    actions: PushButton { visible: root.long; kind: "soft"; text: Tr.t("cmpFolder"); onClicked: compositor.openFolder() }

    // For the computers that already have their own copy of the settings.
    Rectangle {
        visible: root.page === "look" && !compositor.blurred && !theme.hidden.includes("center-blur")
        width: parent.width
        height: advice.implicitHeight + 32
        radius: 16
        color: theme.colors.accentSoft
        Column {
            id: advice
            anchors { left: parent.left; right: choices.left; leftMargin: 20; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 3
            Text { width: parent.width; text: Tr.t("cmpBlurUs"); color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: Tr.t("cmpBlurUsText"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }
        }
        Row {
            id: choices
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 10
            PushButton { kind: "soft"; text: Tr.t("cmpNo"); onClicked: theme.hide("center-blur") }
            PushButton {
                text: Tr.t("cmpYes")
                onClicked: {
                    compositor.addRule("nihility-center", "", { blur: true });
                    // Nothing can be seen behind a solid window.
                    if (theme.transparency < 0.05) {
                        theme.transparency = 0.25;
                        theme.save();
                    }
                }
            }
        }
    }

    Field { visible: root.long; width: Math.min(420, parent.width); placeholderText: Tr.t("cmpSearch"); onTextChanged: root.query = text.trim() }

    Repeater {
        model: root.groups
        Rectangle {
            id: card
            required property string modelData
            readonly property var items: root.items.filter(item => item.group === modelData)
            property bool unfolded: false
            readonly property bool open: !root.long || unfolded || root.query !== ""
            visible: items.some(root.fits)
            width: parent.width
            height: rows.implicitHeight + 28
            radius: 16
            color: theme.colors.surface
            border.width: 1
            border.color: theme.colors.border

            Column {
                id: rows
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14; leftMargin: 20; rightMargin: 20 }
                AbstractButton {
                    id: heading
                    width: parent.width
                    height: 32
                    enabled: root.long && root.query === ""
                    text: root.long ? (Tr.words["cmpMore-" + card.modelData] ? Tr.t("cmpMore-" + card.modelData) : card.modelData) : Tr.t("cmpGroup-" + card.modelData)
                    onClicked: card.unfolded = !card.unfolded
                    HoverHandler { enabled: heading.enabled; cursorShape: Qt.PointingHandCursor }
                    contentItem: Item {
                        Text { anchors.verticalCenter: parent.verticalCenter; text: heading.text; color: heading.visualFocus ? theme.colors.text : theme.colors.accent; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Icon { visible: root.long; anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: 14; height: 14; name: "back"; color: theme.quiet; rotation: card.open ? 270 : 180 }
                    }
                }
                // Built once for the short pages, and when it opens for the long one.
                Repeater {
                    model: card.open ? card.items : []
                    Setting {
                        id: row
                        required property var modelData
                        readonly property string text: "cmp-" + modelData.id
                        visible: !root.long || root.fits(modelData)
                        name: root.long ? modelData.path : Tr.t(text)
                        note: Tr.words[text + "Text"] ? Tr.t(text + "Text") : ""
                        SettingControl { name: row.name; setting: row.modelData; value: compositor.values[row.modelData.id]; onPicked: value => compositor.set(row.modelData.id, value) }
                    }
                }
            }
        }
    }
}
