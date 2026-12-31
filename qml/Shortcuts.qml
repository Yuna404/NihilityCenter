import QtQuick
import QtQuick.Controls.Basic

// The shortcuts of the keyboard by subject: what they do, then their keys.
TunePage {
    id: root
    property string query: ""
    title: Tr.t("shortcuts")
    text: Tr.t("shortcutsText")
    actions: PushButton { text: Tr.t("keyAdd"); onClicked: sheet.show(null) }

    readonly property var groups: [["apps", "grid"], ["windows", "columns"], ["spaces", "desktop"], ["screens", "screens"], ["shots", "image"], ["sound", "sound"], ["session", "power"], ["other", "keyboard"]]
    // One line for each thing to do, with all its keys. The ones that only change a number share a line.
    readonly property var lines: {
        const found = new Map();
        for (const shortcut of compositor.shortcuts) {
            const info = about(shortcut);
            const id = info.series || info.known || shortcut.command + shortcut.action;
            const line = found.get(id) ?? Object.assign({ id: id, shortcuts: [], numbers: [] }, info);
            line.shortcuts.push(shortcut);
            if (info.number && !line.numbers.includes(info.number))
                line.numbers.push(info.number);
            found.set(id, line);
        }
        return [...found.values()].map(line => line.numbers.length > 1 ? Object.assign(line, { text: Tr.t("keySeries-" + line.series).arg(Math.min(...line.numbers)).arg(Math.max(...line.numbers)) }) : line)
            .filter(line => query === "" || (line.text + " " + line.shortcuts.map(one => one.keys + " " + Tr.keys(one.keys).join(" ") + " " + one.action).join(" ")).toLowerCase().includes(query));
    }

    readonly property string first: groups.find(group => lines.some(line => line.group === group[0]))?.[0] ?? ""

    function about(shortcut) {
        const action = shortcut.action;
        if (!shortcut.command) {
            const known = compositor.actions.find(one => one.action === action);
            return known ? { text: Tr.action(known), group: known.group, number: known.number, series: known.number ? known.id : "", icon: "" } : { text: action, group: "other", number: 0, series: "", icon: "" };
        }
        const app = compositor.apps.find(app => app.command === action);
        if (app)
            return { text: Tr.t("keyOpens").arg(app.name), group: "apps", number: 0, series: "", icon: app.icon };
        // What the shells and the usual tools are asked to do.
        const known = compositor.commands.find(one => action.includes(one[0]));
        if (known)
            return { text: Tr.t((Tr.words["act-" + known[1]] ? "act-" : "cmd-") + known[1]), group: known[2], number: 0, series: "", icon: "", known: "command " + known[1] };
        const program = compositor.apps.find(app => app.command.split(" ")[0].split("/").pop() === action.split(" ")[0].split("/").pop());
        return program ? { text: Tr.t("keyOpens").arg(program.name), group: "apps", number: 0, series: "", icon: program.icon } : { text: Tr.t("keyRuns").arg(action), group: "other", number: 0, series: "", icon: "" };
    }
    function told(shortcut) { return about(shortcut).text; }

    component Keys: AbstractButton {
        id: combination
        property string keys
        property string last: "" // the end of a series
        property string does
        height: 34
        leftPadding: 5
        rightPadding: 5
        Accessible.name: Tr.keys(keys).join(" + ") + ", " + does
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            radius: 10
            color: combination.hovered ? theme.colors.accentSoft : "transparent"
            border.width: combination.visualFocus ? 2 : 0
            border.color: theme.colors.accent
            Behavior on color { ColorAnimation { duration: Motion.quick } }
        }
        contentItem: Row {
            spacing: 4
            Repeater {
                model: { const names = Tr.keys(combination.keys); return combination.last ? names.slice(0, -1).concat([names[names.length - 1] + " … " + Tr.keys(combination.last).pop()]) : names; }
                Rectangle {
                    required property string modelData
                    anchors.verticalCenter: parent?.verticalCenter
                    width: Math.max(28, key.implicitWidth + 16)
                    height: 26
                    radius: 7
                    color: theme.colors.surfaceAlt
                    border.width: 1
                    border.color: theme.colors.border
                    Text { id: key; anchors.centerIn: parent; text: parent.modelData; color: theme.colors.text; font.pixelSize: 12; font.weight: Font.DemiBold; textFormat: Text.PlainText }
                }
            }
        }
    }
    component Line: Item {
        id: line
        property string text
        property string icon: ""
        property bool under: false
        default property alias keys: place.data
        width: parent?.width ?? 0
        height: Math.max(under ? 40 : 46, place.implicitHeight + 10)
        MenuIcon { id: picture; visible: line.icon !== ""; anchors.verticalCenter: parent.verticalCenter; width: visible ? 26 : 0; height: 26; source: line.icon; name: line.text }
        Text {
            anchors { left: picture.right; leftMargin: picture.visible ? 12 : line.under ? 24 : 0; right: place.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
            text: line.text
            color: line.under ? theme.quiet : theme.colors.text
            font.pixelSize: 14
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
        Flow { id: place; anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: Math.round(parent.width * 0.52); layoutDirection: Qt.RightToLeft; spacing: 4 }
    }

    Field { width: Math.min(420, parent.width); placeholderText: Tr.t("keySearch"); onTextChanged: root.query = text.trim().toLowerCase() }

    Repeater {
        model: root.groups
        TuneCard {
            id: card
            required property var modelData
            readonly property var lines: root.lines.filter(line => line.group === modelData[0])
            visible: lines.length > 0
            title: Tr.t("keyGroup-" + modelData[0])
            symbol: modelData[1]
            aside: lines.length
            foldable: true
            open: modelData[0] === root.first
            Connections { target: root; function onQueryChanged() { card.open = root.query !== "" || card.modelData[0] === root.first; } }
            Repeater {
                model: card.open ? card.lines : []
                Column {
                    id: entry
                    required property var modelData
                    readonly property bool several: modelData.numbers.length > 1
                    property bool open: false
                    width: parent.width
                    // The keys of a series that only differ by their last one.
                    readonly property var ways: {
                        const found = {};
                        for (const one of modelData.shortcuts) {
                            const held = one.keys.split("+").slice(0, -1).join("+");
                            (found[held] = found[held] ?? []).push(one);
                        }
                        return Object.values(found);
                    }
                    Line {
                        text: entry.modelData.text
                        icon: entry.modelData.icon
                        Repeater {
                            model: entry.several ? entry.ways : entry.modelData.shortcuts.map(one => [one])
                            Keys { required property var modelData; keys: modelData[0].keys; last: modelData.length > 1 ? modelData[modelData.length - 1].keys : ""; does: entry.modelData.text; onClicked: entry.several ? entry.open = !entry.open : sheet.show(modelData[0]) }
                        }
                    }
                    Repeater {
                        model: entry.open ? entry.modelData.shortcuts : []
                        Line {
                            required property var modelData
                            under: true
                            text: root.told(modelData)
                            Keys { keys: parent.parent.modelData.keys; does: parent.parent.text; onClicked: sheet.show(parent.parent.modelData) }
                        }
                    }
                }
            }
        }
    }
    Text { visible: root.lines.length === 0; text: Tr.t("keyNothing"); color: theme.quiet; font.pixelSize: 14 }

    ShortcutSheet { id: sheet; told: root.told }
}
