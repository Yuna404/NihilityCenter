import QtQuick
import QtQuick.Controls.Basic

// The rules of the windows: for these applications, do this.
TunePage {
    id: root
    title: Tr.t("rules")
    text: Tr.t("rulesText")
    actions: PushButton { text: Tr.t("ruleAdd"); onClicked: sheet.show(-1) }

    // The rules in words, each with its place in the files.
    readonly property var items: compositor.rules.map((rule, index) => {
        const apps = rule.apps.map(app => compositor.who(app));
        const titles = rule.titles.map(title => "« " + compositor.plain(title).replace(/^\(([^()]*)\)$/, "$1").replace(/\|/g, " / ") + " »").join(", ");
        const game = rule.other.length === 1 && /^content_type\W+game\W*$/.test(rule.other[0]);
        const names = [...new Set(apps.map(app => app.name))];
        return {
            index: index, rule: rule, icons: apps.slice(0, 4), game: game,
            name: names.length > 3 ? Tr.t("ruleAnd").arg(names.slice(0, 3).join(", ")).arg(names.length - 3) : names.join(", ") || (titles ? Tr.t("ruleNamed").arg(titles) : game ? Tr.t("ruleGames") : rule.other.join(", ") || Tr.t("ruleAll")),
            detail: apps.length > 0 && titles ? Tr.t("ruleOnly").arg(titles) : apps.length > 0 && rule.other.length > 0 ? Tr.t("ruleUnder") : "",
            effects: effects(rule),
            usual: game || apps.some(app => app.known)
        };
    })
    readonly property var usual: items.filter(item => item.usual)
    readonly property var special: items.filter(item => !item.usual)

    function effects(rule) {
        const done = compositor.effects.filter(effect => rule.effects[effect.id] !== undefined).map(effect => {
            const value = rule.effects[effect.id];
            const name = Tr.t("rule-" + effect.id);
            return effect.type === "bool" ? { text: value ? name : Tr.t("ruleNot").arg(name), on: value } : { text: name + " " + (effect.percent ? Math.round(value * 100) + " %" : effect.type === "size" ? String(value).replace("x", " × ") : Tr.words["cmpValue-" + value] ? Tr.t("cmpValue-" + value).toLowerCase() : value), on: true };
        });
        return rule.hidden > 0 ? done.concat([{ text: Tr.t("ruleMore").arg(rule.hidden), on: false }]) : done;
    }

    component Cards: Grid {
        id: grid
        property var items: []
        width: parent.width
        columns: width > 700 ? 2 : 1
        spacing: 14
        Repeater {
            model: grid.items.length
            AbstractButton {
                id: card
                required property int index
                readonly property var item: grid.items[index] ?? ({ icons: [], effects: [], name: "", detail: "" })
                width: (grid.width - (grid.columns - 1) * grid.spacing) / grid.columns
                height: 108
                text: item.name
                Accessible.name: text + ", " + item.effects.map(effect => effect.text).join(", ")
                onClicked: sheet.show(item.index)
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: 16
                    color: card.hovered ? theme.cardHover : theme.card
                    border.width: card.visualFocus ? 2 : 1
                    border.color: card.visualFocus ? theme.colors.accent : theme.colors.border
                    Behavior on color { ColorAnimation { duration: Motion.quick } }
                    Ripple { control: card; radius: parent.radius }
                }
                contentItem: Item {
                    Item {
                        id: pictures
                        x: 16
                        y: 14
                        width: card.item.icons.length > 0 ? 38 + (card.item.icons.length - 1) * 29 : 38
                        height: 38
                        Rectangle {
                            visible: card.item.icons.length === 0
                            anchors.fill: parent
                            radius: 11
                            color: theme.colors.accentSoft
                            Icon { anchors.centerIn: parent; width: 20; height: 20; name: card.item.game ? "game" : "rule"; color: theme.colors.accent }
                        }
                        Repeater {
                            model: card.item.icons
                            Rectangle {
                                required property var modelData
                                required property int index
                                x: index * 29
                                width: 38
                                height: 38
                                radius: 11
                                color: theme.colors.surfaceAlt
                                border.width: 2
                                border.color: card.hovered ? theme.colors.surfaceHover : theme.colors.surface
                                MenuIcon { anchors.centerIn: parent; width: 28; height: 28; source: parent.modelData.icon; name: parent.modelData.name }
                            }
                        }
                    }
                    Column {
                        anchors { left: pictures.right; leftMargin: 12; right: arrow.left; rightMargin: 10; verticalCenter: pictures.verticalCenter }
                        spacing: 2
                        Text { width: parent.width; text: card.text; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold; elide: Text.ElideRight; textFormat: Text.PlainText }
                        Text { visible: text !== ""; width: parent.width; text: card.item.detail; color: theme.quiet; font.pixelSize: 12; elide: Text.ElideRight; textFormat: Text.PlainText }
                    }
                    Icon { id: arrow; anchors { right: parent.right; rightMargin: 16; verticalCenter: pictures.verticalCenter } width: 14; height: 14; name: "back"; rotation: 180; color: theme.quiet }
                    Flow {
                        anchors { left: parent.left; right: parent.right; top: pictures.bottom; leftMargin: 16; rightMargin: 16; topMargin: 12 }
                        height: 26
                        spacing: 6
                        clip: true
                        Repeater {
                            model: card.item.effects
                            Rectangle {
                                required property var modelData
                                width: Math.min(parent.width, word.implicitWidth + 20)
                                height: 26
                                radius: 13
                                color: modelData.on ? theme.colors.accentSoft : theme.colors.surfaceAlt
                                Text { id: word; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.width - 16); text: parent.modelData.text; color: parent.modelData.on ? theme.colors.accent : theme.quiet; font.pixelSize: 12; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                            }
                        }
                    }
                }
            }
        }
    }

    Cards { visible: root.usual.length > 0; items: root.usual }
    Rectangle {
        visible: root.usual.length === 0
        width: parent.width
        height: 150
        radius: 16
        color: theme.card
        border.width: 1
        border.color: theme.colors.border
        Column {
            anchors.centerIn: parent
            spacing: 14
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: Tr.t("ruleNone"); color: theme.quiet; font.pixelSize: 14 }
            PushButton { anchors.horizontalCenter: parent.horizontalCenter; text: Tr.t("ruleFirst"); onClicked: sheet.show(-1) }
        }
    }

    // The windows of the system, and what the menu does not know.
    AbstractButton {
        id: fold
        property bool open: false
        visible: root.special.length > 0
        width: parent.width
        height: implicitContentHeight + 8
        text: Tr.t("ruleSpecial")
        onClicked: open = !open
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        contentItem: Item {
            implicitHeight: about.implicitHeight
            Column {
                id: about
                anchors { left: parent.left; right: arrow.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                spacing: 3
                Text { text: fold.text + "  ·  " + root.special.length; color: fold.visualFocus ? theme.colors.accent : theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                Text { width: parent.width; text: Tr.t("ruleSpecialText"); color: theme.quiet; font.pixelSize: 12; wrapMode: Text.WordWrap }
            }
            Icon { id: arrow; anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter } width: 14; height: 14; name: "back"; color: theme.quiet; rotation: fold.open ? 270 : 180 }
        }
    }
    Cards { visible: fold.visible && fold.open; items: root.special }

    RuleSheet { id: sheet }
}
