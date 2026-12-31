import QtQuick
import QtQuick.Controls.Basic

// The rules of the windows: for this application, do this.
TunePage {
    id: root
    title: Tr.t("rules")
    text: Tr.t("rulesText")
    actions: PushButton { text: Tr.t("ruleAdd"); onClicked: sheet.show(-1) }

    function named(rule) {
        const apps = rule.apps.map(app => compositor.plain(app));
        const titles = rule.titles.map(title => "« " + compositor.plain(title) + " »");
        return apps.concat(titles).join(", ") || (rule.other.length > 0 ? rule.other.join(", ") : Tr.t("ruleAll"));
    }
    function told(rule) {
        const done = compositor.effects.filter(effect => rule.effects[effect.id] !== undefined).map(effect => {
            const value = rule.effects[effect.id];
            const name = Tr.t("rule-" + effect.id);
            return effect.type !== "bool" ? name + " " + (effect.id === "opacity" || effect.id === "width" ? Math.round(value * 100) + " %" : Tr.words["cmpValue-" + value] ? Tr.t("cmpValue-" + value) : value) : value ? name : Tr.t("ruleNot").arg(name);
        });
        if (rule.hidden > 0)
            done.push(Tr.t("ruleMore").arg(rule.hidden));
        return done.join("  ·  ");
    }

    Rectangle {
        visible: compositor.rules.length > 0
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
                model: compositor.rules.length
                AbstractButton {
                    id: row
                    required property int index
                    readonly property var rule: compositor.rules[index] ?? ({ apps: [], titles: [], other: [], effects: {}, hidden: 0 })
                    width: parent.width
                    height: 58
                    text: root.named(rule)
                    onClicked: sheet.show(index)
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    background: Rectangle {
                        radius: 11
                        color: row.hovered ? theme.colors.surfaceHover : "transparent"
                        border.width: row.visualFocus ? 2 : 0
                        border.color: theme.colors.accent
                        Behavior on color { ColorAnimation { duration: Motion.quick } }
                        Ripple { control: row; radius: parent.radius }
                    }
                    contentItem: Item {
                        Column {
                            anchors { left: parent.left; right: arrow.left; leftMargin: 12; rightMargin: 12; verticalCenter: parent.verticalCenter }
                            spacing: 3
                            Text { width: parent.width; text: row.text; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                            Text { width: parent.width; text: root.told(row.rule); color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight; textFormat: Text.PlainText }
                        }
                        Icon { id: arrow; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } width: 14; height: 14; name: "back"; rotation: 180; color: theme.quiet }
                    }
                }
            }
        }
    }
    Text { visible: compositor.rules.length === 0; text: Tr.t("ruleNone"); color: theme.quiet; font.pixelSize: 14 }

    RuleSheet { id: sheet }
}
