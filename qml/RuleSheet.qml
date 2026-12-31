import QtQuick
import QtQuick.Controls.Basic

// One rule: which applications, and what happens to their windows. Nothing is written before the last button.
Sheet {
    id: sheet

    readonly property var empty: ({ apps: [], titles: [], other: [], effects: {}, hidden: 0, single: true })
    property int index: -1
    property var rule: empty
    property var draft: ({}) // the effects
    property var apps: [] // regular expressions
    property string kind: "has" // how the title is compared: "has", "exact" or "raw"
    property string shown: "" // the title when it opened
    property bool advanced: false
    readonly property bool fresh: index < 0
    readonly property string title: caption.text === "" ? "" : caption.text === shown && kind === kindOf(rule.titles[0] ?? "") ? rule.titles[0]
        : kind === "raw" ? caption.text : kind === "exact" ? compositor.expression([caption.text]) : compositor.containing(caption.text)
    readonly property bool complete: (apps.length > 0 || title !== "" || rule.other.length > 0 || !rule.single) && (!fresh || Object.keys(draft).length > 0)
    readonly property var ideas: [["glass", { blur: true, opacity: 0.9 }], ["free", { floating: true }], ["full", { fullscreen: true }], ["secret", { hidden: true }]]
        .filter(idea => Object.keys(idea[1]).every(id => compositor.effects.some(effect => effect.id === id)))

    function kindOf(title) {
        const text = compositor.plain(title);
        return title === "" || title === compositor.containing(text) ? "has" : title === compositor.expression([text]) ? "exact" : "raw";
    }
    function show(one) {
        index = one;
        rule = one < 0 ? empty : compositor.rules[one];
        draft = Object.assign({}, rule.effects);
        apps = rule.apps;
        const title = rule.titles[0] ?? "";
        kind = kindOf(title);
        shown = kind === "raw" ? title : compositor.plain(title);
        caption.text = shown;
        advanced = title !== "" || compositor.effects.some(effect => effect.group === "more" && draft[effect.id] !== undefined);
        view.contentY = 0;
        compositor.refreshWindows();
        screens.refresh();
        open();
    }
    function put(id, value) {
        const next = Object.assign({}, draft);
        if (value === undefined)
            delete next[id];
        else {
            next[id] = value;
            // Two sizes cannot go in the same rule.
            delete next[compositor.effects.find(effect => effect.id === id)?.against];
        }
        draft = next;
    }
    function accept() {
        // A field that still has the cursor gives its value first.
        done.forceActiveFocus();
        if (fresh)
            compositor.addRule(apps, title, draft);
        else {
            if (rule.single && (JSON.stringify(apps) !== JSON.stringify(rule.apps) || title !== (rule.titles[0] ?? "")))
                compositor.matchRule(index, apps, title);
            // What goes away first: its place may be needed.
            for (const gone of [true, false])
                for (const effect of compositor.effects)
                    if (draft[effect.id] !== rule.effects[effect.id] && (draft[effect.id] === undefined) === gone)
                        compositor.changeRule(index, effect.id, draft[effect.id]);
        }
        close();
    }

    component Heading: Text { width: parent.width; topPadding: 6; color: theme.colors.text; font.pixelSize: 16; font.weight: Font.DemiBold }
    component Effects: TuneCard {
        id: block
        property string group
        color: theme.colors.surface
        Repeater {
            model: compositor.effects.filter(effect => effect.group === block.group)
            Setting {
                id: line
                required property var modelData
                readonly property bool used: sheet.draft[modelData.id] !== undefined
                readonly property bool plain: modelData.type === "bool"
                // The screens that are there, rather than a name to write.
                readonly property var setting: modelData.id === "output" && screens.items.length > 0 ? Object.assign({}, modelData, { type: "enum", choices: screens.items.map(screen => screen.name) }) : modelData
                name: Tr.t("rule-" + modelData.id)
                note: Tr.words["rule-" + modelData.id + (compositor.name === "Niri" ? "Niri" : "Text")] ? Tr.t("rule-" + modelData.id + (compositor.name === "Niri" ? "Niri" : "Text")) : Tr.words["rule-" + modelData.id + "Text"] ? Tr.t("rule-" + modelData.id + "Text") : ""
                Row {
                    spacing: 12
                    SettingControl { visible: line.used && !line.plain; active: visible; name: line.name; setting: line.setting; value: sheet.draft[line.modelData.id]; onPicked: value => sheet.put(line.modelData.id, value) }
                    Segments {
                        name: line.name
                        plain: "auto"
                        values: line.plain ? ["auto", "yes", "no"] : ["auto", "set"]
                        current: !line.used ? "auto" : !line.plain ? "set" : sheet.draft[line.modelData.id] ? "yes" : "no"
                        label: value => Tr.t("rulePick-" + value)
                        onPicked: value => sheet.put(line.modelData.id, value === "auto" ? undefined : value === "yes" ? true : value === "no" ? false : line.setting.type === "enum" && !line.setting.choices.includes(line.modelData.start) ? line.setting.choices[0] : line.modelData.start)
                    }
                }
            }
        }
    }

    width: Math.min(760, parent.width - 60)
    contentItem: Column {
        spacing: 16
        Text { width: parent.width; text: Tr.t(sheet.fresh ? "ruleNew" : "ruleEdit"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold }
        Flickable {
            id: view
            width: parent.width
            height: Math.min(contentHeight, Math.max(160, (sheet.parent?.height ?? 0) - 230))
            contentHeight: body.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            Column {
                id: body
                width: parent.width - 14
                spacing: 12

                Heading { text: "1.  " + Tr.t("ruleWho"); topPadding: 0 }
                Flow {
                    visible: sheet.rule.single
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: sheet.apps
                        Rectangle {
                            id: chip
                            required property string modelData
                            required property int index
                            readonly property var app: compositor.who(modelData)
                            width: Math.min(parent.width, label.implicitWidth + 82)
                            height: 42
                            radius: 21
                            color: theme.colors.accentSoft
                            MenuIcon { id: icon; x: 10; anchors.verticalCenter: parent.verticalCenter; width: 26; height: 26; source: chip.app.icon ?? ""; name: chip.app.name }
                            Text { id: label; anchors { left: icon.right; leftMargin: 9; right: out.left; verticalCenter: parent.verticalCenter } text: chip.app.name; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                            AbstractButton {
                                id: out
                                anchors { right: parent.right; rightMargin: 4 }
                                width: 32
                                height: 42
                                Accessible.name: Tr.t("remove") + " " + chip.app.name
                                onClicked: sheet.apps = sheet.apps.filter((app, place) => place !== chip.index)
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                                contentItem: Item { Icon { anchors.centerIn: parent; name: "close"; width: 13; height: 13; color: out.hovered || out.visualFocus ? theme.colors.danger : theme.quiet } }
                            }
                        }
                    }
                    AppPicker {
                        height: 42
                        windows: true
                        kind: sheet.apps.length === 0 && sheet.rule.other.length === 0 ? "primary" : "soft"
                        text: "+  " + Tr.t(sheet.apps.length === 0 ? "rulePickOne" : "rulePickMore")
                        without: app => sheet.apps.includes(compositor.expression(app.names))
                        onPicked: app => sheet.apps = sheet.apps.concat([compositor.expression(app.names)])
                    }
                }
                Text {
                    visible: text !== ""
                    width: parent.width
                    text: !sheet.rule.single ? Tr.t("ruleSeveral") + "\n" + sheet.rule.apps.concat(sheet.rule.titles, sheet.rule.other).join("\n") : sheet.rule.other.length > 0 ? /^content_type\W+game\W*$/.test(sheet.rule.other.join()) ? Tr.t("ruleOtherGames") : Tr.t("ruleOther") + " " + sheet.rule.other.join(", ") : ""
                    color: theme.quiet
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                }

                Heading { text: "2.  " + Tr.t("ruleWhat") }
                Flow {
                    visible: sheet.fresh
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: sheet.ideas
                        PushButton {
                            required property var modelData
                            readonly property bool used: Object.keys(modelData[1]).every(id => sheet.draft[id] === modelData[1][id])
                            kind: used ? "primary" : "soft"
                            text: Tr.t("ruleIdea-" + modelData[0])
                            Accessible.checked: used
                            onClicked: { const was = used; for (const id in modelData[1]) sheet.put(id, was ? undefined : modelData[1][id]); }
                        }
                    }
                }
                Effects { group: "look"; title: Tr.t("ruleGroup-look") }
                Effects { group: "open"; title: Tr.t("ruleGroup-open") }

                AbstractButton {
                    id: more
                    width: parent.width
                    height: 34
                    text: Tr.t("ruleGroup-more")
                    onClicked: sheet.advanced = !sheet.advanced
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    contentItem: Item {
                        Text { anchors.verticalCenter: parent.verticalCenter; text: more.text; color: more.visualFocus ? theme.colors.accent : theme.quiet; font.pixelSize: 14; font.weight: Font.DemiBold }
                        Icon { anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter } width: 14; height: 14; name: "back"; color: theme.quiet; rotation: sheet.advanced ? 270 : 180 }
                    }
                }
                Effects { visible: sheet.advanced; group: "more" }
                TuneCard {
                    visible: sheet.advanced && sheet.rule.single
                    title: Tr.t("ruleTitle")
                    Setting {
                        name: Tr.t(sheet.kind === "raw" ? "ruleTitleRaw" : "ruleTitleHas")
                        note: Tr.t(sheet.kind === "raw" ? "ruleExpression" : "ruleTitleText")
                        Row {
                            spacing: 10
                            Segments { visible: sheet.kind !== "raw"; name: Tr.t("ruleTitle"); values: ["has", "exact"]; current: sheet.kind; label: value => Tr.t("ruleTitle-" + value); onPicked: value => sheet.kind = value }
                            Field { id: caption; width: 200; Accessible.name: Tr.t("ruleTitle") }
                        }
                    }
                }
                Text { visible: sheet.rule.hidden > 0; width: parent.width; text: Tr.t("ruleKept").arg(sheet.rule.hidden); color: theme.quiet; font.pixelSize: 12; wrapMode: Text.WordWrap }
            }
        }
        Flow {
            width: parent.width
            layoutDirection: Qt.RightToLeft
            spacing: 10
            PushButton { id: done; enabled: sheet.complete; text: Tr.t(sheet.fresh ? "ruleCreate" : "cmpSave"); onClicked: sheet.accept() }
            PushButton { visible: !sheet.fresh; kind: "danger"; text: Tr.t("remove"); onClicked: { compositor.removeRule(sheet.index); sheet.close(); } }
            PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: sheet.close() }
        }
    }
}
