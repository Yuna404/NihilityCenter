import QtQuick
import QtQuick.Controls.Basic

// One rule: which window, and what happens to it. Nothing is written before the last button.
Sheet {
    id: sheet

    property int index: -1
    property var rule: ({ apps: [], titles: [], other: [], effects: {}, hidden: 0, single: true })
    property var draft: ({})
    readonly property bool fresh: index < 0
    readonly property var unused: compositor.effects.filter(effect => draft[effect.id] === undefined && draft[effect.against] === undefined)
    readonly property bool complete: (app.text.trim() !== "" || caption.text.trim() !== "" || !rule.single) && (!fresh || Object.keys(draft).length > 0)

    function show(one) {
        index = one;
        rule = one < 0 ? { apps: [], titles: [], other: [], effects: {}, hidden: 0, single: true } : compositor.rules[one];
        draft = one < 0 ? { blur: true } : Object.assign({}, rule.effects);
        app.text = rule.apps[0] ?? "";
        caption.text = rule.titles[0] ?? "";
        compositor.refreshWindows();
        open();
    }
    function put(id, value) {
        const next = Object.assign({}, draft);
        if (value === undefined)
            delete next[id];
        else
            next[id] = value;
        draft = next;
    }
    function accept() {
        // A field that still has the cursor gives its value first.
        done.forceActiveFocus();
        if (fresh)
            compositor.addRule(app.text.trim(), caption.text.trim(), draft);
        else {
            if (rule.single && (app.text !== (rule.apps[0] ?? "") || caption.text !== (rule.titles[0] ?? "")))
                compositor.matchRule(index, app.text, caption.text);
            for (const effect of compositor.effects)
                if (draft[effect.id] !== rule.effects[effect.id])
                    compositor.changeRule(index, effect.id, draft[effect.id]);
        }
        close();
    }

    width: Math.min(620, parent.width - 60)
    contentItem: Column {
        spacing: 16
        Text { width: parent.width; text: Tr.t(sheet.fresh ? "ruleNew" : "ruleEdit"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold }
        Flickable {
            width: parent.width
            height: Math.min(contentHeight, Math.max(160, (sheet.parent?.height ?? 0) - 260))
            contentHeight: body.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            Column {
                id: body
                width: parent.width - 12

                Setting {
                    visible: sheet.fresh && compositor.windows.length > 0
                    name: Tr.t("rulePick")
                    note: Tr.t("rulePickText")
                    Choice {
                        width: 280
                        Accessible.name: Tr.t("rulePick")
                        values: compositor.windows
                        current: undefined
                        label: window => window ? window.app + (window.title ? "  ·  " + window.title : "") : Tr.t("ruleChoose")
                        onPicked: window => { app.text = window.app; caption.text = ""; }
                    }
                }
                Setting { visible: sheet.rule.single; name: Tr.t("ruleApp"); note: sheet.fresh ? "" : Tr.t("ruleExpression"); Field { id: app; width: 280; placeholderText: Tr.t("cmpExample").arg("org.kde.dolphin"); Accessible.name: Tr.t("ruleApp") } }
                Setting { visible: sheet.rule.single; name: Tr.t("ruleTitle"); note: Tr.t("ruleTitleText"); Field { id: caption; width: 280; Accessible.name: Tr.t("ruleTitle") } }
                Text {
                    visible: !sheet.rule.single
                    width: parent.width
                    bottomPadding: 8
                    text: Tr.t("ruleSeveral") + "\n" + sheet.rule.apps.concat(sheet.rule.titles, sheet.rule.other).join("\n")
                    color: theme.quiet
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                }
                Rectangle { width: parent.width; height: 1; color: theme.colors.border }

                Repeater {
                    model: compositor.effects
                    Setting {
                        id: line
                        required property var modelData
                        visible: sheet.draft[modelData.id] !== undefined
                        name: Tr.t("rule-" + modelData.id)
                        note: Tr.words["rule-" + modelData.id + "Text"] ? Tr.t("rule-" + modelData.id + "Text") : ""
                        Row {
                            spacing: 10
                            SettingControl { name: line.name; setting: line.modelData; value: sheet.draft[line.modelData.id]; onPicked: value => sheet.put(line.modelData.id, value) }
                            AbstractButton {
                                id: out
                                width: 30
                                height: 38
                                Accessible.name: Tr.t("remove")
                                onClicked: sheet.put(line.modelData.id, undefined)
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                                contentItem: Item { Icon { anchors.centerIn: parent; name: "close"; width: 14; height: 14; color: out.hovered || out.visualFocus ? theme.colors.danger : theme.quiet } }
                            }
                        }
                    }
                }
                Setting {
                    visible: sheet.unused.length > 0
                    name: Tr.t("ruleEffect")
                    note: sheet.rule.hidden > 0 ? Tr.t("ruleKept").arg(sheet.rule.hidden) : ""
                    Choice {
                        width: 280
                        Accessible.name: Tr.t("ruleEffect")
                        values: sheet.unused
                        current: undefined
                        label: effect => effect ? Tr.t("rule-" + effect.id) : Tr.t("ruleChoose")
                        onPicked: effect => sheet.put(effect.id, effect.start)
                    }
                }
            }
        }
        Flow {
            width: parent.width
            layoutDirection: Qt.RightToLeft
            spacing: 10
            PushButton { id: done; enabled: sheet.complete; text: Tr.t(sheet.fresh ? "ruleAdd" : "cmpSave"); onClicked: sheet.accept() }
            PushButton { visible: !sheet.fresh; kind: "danger"; text: Tr.t("remove"); onClicked: { compositor.removeRule(sheet.index); sheet.close(); } }
            PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: sheet.close() }
        }
    }
}
